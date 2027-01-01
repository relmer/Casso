#include "Pch.h"

#include "FixtureProvider.h"
#include "GuestSession.h"
#include "HResultAssert.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Debugger/AppleWinFormatter.h"
#include "Debugger/BinaryImageReader.h"
#include "Debugger/CDebug/Cc65Notice.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/DwarfLocation.h"
#include "Debugger/CDebug/ElfDebugFileBuilder.h"
#include "Debugger/CDebug/ElfImage.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/CDebug/ICLocationContext.h"
#include "Debugger/CFrameUnwinder.h"
#include "Debugger/CSessionWatches.h"
#include "Debugger/CSoftRegisters.h"
#include "Debugger/CSoftStackRows.h"
#include "Debugger/CallStackHistory.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DebugSessionView.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/RegisterHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/IDebugNotificationSink.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/SynchronousRunDriver.h"
#include "DebuggerTests/MockCc65NoticePrefs.h"
#include "EmuTests/InlineWorkQueue.h"
#include "Shell/ScratchCallReplayer.h"
#include "Ui/Debugger/AutoWatchBuilder.h"
#include "Ui/Debugger/CVariableTips.h"
#include "Ui/Debugger/DebugViewBuilder.h"
#include "Ui/Debugger/Cc65NoticeInfobar.h"
#include "UiTests/InMemoryFileSystem.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CSourceDebuggingTests
//
//  The llvm-mos bounce program, loaded from its ELF as a program on an
//  enhanced //e: its segments go to memory, the PC to its entry point, and
//  after two seconds the ball has bounced and is on the text screen.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CSourceDebuggingTests)
{
public:

    static constexpr uint64_t  kSettleCycles = 2'000'000;
    static constexpr uint64_t  kRunCycles    = 2'046'000;     // two seconds at 1.023 MHz
    static constexpr int       kBitsPerByte  = 8;


    TEST_METHOD (BounceLoadedFromItsElfRunsAndBounces)
    {
        FixtureProvider           fixtures;
        TestMachine               machine ("Apple2eEnhanced");
        std::vector<Byte>         bytes;
        BinaryImage               image;
        ElfImage                  elf;
        std::string               error;
        std::vector<std::string>  rows;
        const ElfSymbol         * bounces = nullptr;
        Word                      count   = 0;



        AssertSucceeded (fixtures.OpenFixture ("Debugger/LlvmMos/bounce.sys.elf", bytes), L"the ELF fixture is missing");
        AssertSucceeded (BinaryImageReader::Read (bytes, std::nullopt, std::nullopt, image, error), TextEncoding::NarrowToWide (error).c_str());
        AssertSucceeded (ElfImage::Parse (bytes, elf, error), TextEncoding::NarrowToWide (error).c_str());

        Assert::IsTrue (image.format == BinaryFormat::Elf, L"an ELF is read as an ELF");
        Assert::IsTrue (image.entry.has_value(), L"an ELF has an entry point");

        bounces = elf.FindSymbol ("bounces");
        Assert::IsNotNull (bounces, L"the ELF has the bounces symbol");

        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (kSettleCycles);

        for (const BinarySegment & segment : image.segments)
        {
            for (size_t i = 0; i < segment.bytes.size(); i++)
            {
                machine.GetMemoryBus().WriteByte ((Word) (segment.address + i), segment.bytes[i]);
            }
        }

        machine.GetCpu()->SetPC (*image.entry);
        machine.GetRunner().RunCycles (kRunCycles);

        count = (Word) (machine.GetMemoryBus().ReadByte ((Word) bounces->value)
                        | (machine.GetMemoryBus().ReadByte ((Word) (bounces->value + 1)) << kBitsPerByte));
        GuestSession::CollectRows (machine, rows);

        for (const std::string & row : rows)
        {
            Logger::WriteMessage ((row + "\n").c_str());
        }

        Assert::IsTrue (count > 0, L"the ball has bounced");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "C DEMO - BOUNCES:"), L"the title is on the screen");
        Assert::IsTrue (GuestSession::AnyRowContains (rows, "*"), L"the ball is on the screen");
    }


    //  The bounce program loaded on a machine and its C debug info, with the
    //  machine stopped at the ELF's entry point.
    struct Bounce
    {
        TestMachine                   machine { "Apple2eEnhanced" };
        MachineDebugTarget            target  { machine };
        std::shared_ptr<CDebugInfo>   info;

        Bounce()
        {
            FixtureProvider           fixtures;
            std::vector<Byte>         bytes;
            BinaryImage               image;
            DebugFile                 file;
            std::vector<std::string>  notes;
            std::string               error;

            AssertSucceeded (fixtures.OpenFixture ("Debugger/LlvmMos/bounce.sys.elf", bytes), L"the ELF fixture is missing");
            AssertSucceeded (BinaryImageReader::Read (bytes, std::nullopt, std::nullopt, image, error), TextEncoding::NarrowToWide (error).c_str());
            AssertSucceeded (ElfDebugFileBuilder::Build (bytes, "bounce.sys.elf", file, notes, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::IsNotNull (file.cDebugInfo.get(), L"the ELF has C debug info");

            info = std::const_pointer_cast<CDebugInfo> (file.cDebugInfo);

            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            machine.GetRunner().RunCycles (kSettleCycles);

            for (const BinarySegment & segment : image.segments)
            {
                for (size_t i = 0; i < segment.bytes.size(); i++)
                {
                    machine.GetMemoryBus().WriteByte ((Word) (segment.address + i), segment.bytes[i]);
                }
            }

            machine.GetCpu()->SetPC (*image.entry);
        }

        uint32_t  GetPc()
        {
            return target.GetRegisters().pc;
        }

        Word  GetSoftStackPointer()
        {
            return CWatchContext::ReadSoftStackPointer (target, info->registerMap);
        }

        //  Runs instruction by instruction until `isAt` is true of the PC.
        bool  TryRunTo (const std::function<bool (uint32_t pc)> & isAt)
        {
            for (uint64_t i = 0; i < kMaxInstructions; i++)
            {
                if (isAt (GetPc()))
                {
                    return true;
                }

                machine.GetCpu()->StepOne();
            }

            return false;
        }

        bool  IsStatement (uint32_t pc) const
        {
            return std::ranges::any_of (info->lines, [pc] (const CLineRow & row) { return row.address == pc && row.isStatement && !row.isEndSequence; });
        }

        int  FindFunction (std::string_view name) const
        {
            for (size_t i = 0; i < info->functions.size(); i++)
            {
                if (info->functions[i].name == name)
                {
                    return (int) i;
                }
            }

            return -1;
        }
    };

    static constexpr uint64_t  kMaxInstructions = 5'000'000;
    static constexpr int       kMaxMainStops    = 200;
    static constexpr int       kMaxTrips        = 200;


    //  The machine read straight from the CPU and the bus, for the values a
    //  watch is checked against.
    struct DirectContext : ICLocationContext
    {
        Bounce  & bounce;

        explicit DirectContext (Bounce & b) : bounce (b) {}

        bool TryReadRegister (const CRegister & reg, uint32_t & value) const override
        {
            Cpu6502Registers  registers = bounce.target.GetRegisters();
            Word              rc0       = bounce.info->registerMap.GetRc0();
            MemoryBus       & bus       = bounce.machine.GetMemoryBus();

            switch (reg.kind)
            {
                case CRegisterKind::A:  value = registers.a; break;
                case CRegisterKind::X:  value = registers.x; break;
                case CRegisterKind::Y:  value = registers.y; break;
                case CRegisterKind::P:  value = registers.p; break;
                case CRegisterKind::Rc: value = bus.ReadByte ((Word) (rc0 + reg.index)); break;
                case CRegisterKind::Rs: value = (uint32_t) (bus.ReadByte ((Word) (rc0 + 2 * reg.index)) | (bus.ReadByte ((Word) (rc0 + 2 * reg.index + 1)) << kBitsPerByte)); break;
                default:                return false;
            }

            value = reg.isBit ? (value >> reg.bit) & 1 : value;
            return true;
        }

        bool TryReadMemory (uint32_t address, Byte & value) const override
        {
            value = bounce.machine.GetMemoryBus().ReadByte ((Word) address);
            return true;
        }

        bool TryGetFrameBase (uint32_t & value) const override
        {
            (void) value;
            return false;
        }
    };


    //  A variable's value read straight from the machine. False where the
    //  location is relative to RS0 and RS0 isn't set up, or to a frame base,
    //  which this reading doesn't cover.
    static bool TryReadDirect (Bounce & bounce, const CVariable & variable, CValueBytes & out)
    {
        const CLocationExpression  * expression = DwarfLocation::FindExpression (variable.location, bounce.GetPc());
        uint32_t                     size       = CTypeFormatter::GetSize (*bounce.info, variable.type);
        DirectContext                direct (bounce);

        out = CValueBytes();

        if (expression == nullptr || expression->pieces.empty())
        {
            out.bytes.assign (size, 0);
            out.states.assign (size, CByteState::OptimizedOut);
            out.missingText = CTypeFormatter::GetNotLiveDetail (variable.location, bounce.GetPc());
            return true;
        }

        for (const CLocationPiece & piece : expression->pieces)
        {
            if (piece.kind == CPieceKind::FrameOffset || (piece.kind == CPieceKind::RegisterOffset && bounce.GetSoftStackPointer() == 0))
            {
                return false;
            }
        }

        AssertSucceeded (DwarfLocation::Read (*expression, size, direct, out));
        return true;
    }


    //  Each variable in scope at the PC, its watch row against the value read
    //  straight from the machine. Returns the variables that had a value.
    static int CheckScope (Bounce & bounce, int inlinedCall, const std::vector<CWatchRow> & rows)
    {
        int  withValue = 0;

        for (int index : bounce.info->GetVariablesInScopeAt (bounce.GetPc(), inlinedCall))
        {
            const CVariable  & variable = bounce.info->variables[index];
            CValueBytes        direct;
            std::string        expected;
            auto               row      = std::ranges::find_if (rows, [&variable] (const CWatchRow & r) { return r.depth == 0 && r.path == variable.name; });
            std::wstring       what     = std::format (L"{} at ${:04X}", TextEncoding::NarrowToWide (variable.name), bounce.GetPc());

            Assert::IsTrue (row != rows.end(), what.c_str());

            if (!TryReadDirect (bounce, variable, direct))
            {
                continue;
            }

            expected = CTypeFormatter::FormatValue (*bounce.info, variable.type, direct, nullptr);
            Logger::WriteMessage (std::format ("  {} = {}\n", variable.name, row->value).c_str());
            Assert::AreEqual (expected, row->value, what.c_str());
            withValue += CTypeFormatter::GetMissingText (direct).empty() ? 1 : 0;
        }

        return withValue;
    }


    //  One stop in step: each variable in scope against the machine, and the
    //  members of the ball `b` points at against the bytes there. Returns
    //  the variables that had a value.
    static int CheckStepStop (Bounce & bounce)
    {
        CWatchContext           context   (bounce.target, *bounce.info, { bounce.GetPc(), bounce.GetSoftStackPointer() });
        CWatchEvaluator         evaluator (bounce.info, context, nullptr);
        std::vector<int>        chain     = bounce.info->GetInlineChainAt (bounce.GetPc());
        std::vector<CWatchRow>  rows      = evaluator.GetFrameRows();
        int                     withValue = 0;

        Logger::WriteMessage (std::format ("stop ${:04X}\n", bounce.GetPc()).c_str());
        withValue = CheckScope (bounce, chain.back(), rows);

        for (const CWatchRow & member : rows)
        {
            Word  address = 0;

            if (member.path.starts_with ("b->") && !member.isError && !member.targets.empty())
            {
                address = member.targets[0].address;
                Assert::AreEqual (CTypeFormatter::FormatValue (*bounce.info, member.type,
                                                               { { bounce.machine.GetMemoryBus().ReadByte (address) }, { CByteState::Available } }, nullptr),
                                  member.value, TextEncoding::NarrowToWide (member.path).c_str());
            }
        }

        return withValue;
    }


    //  At every statement of one inlined call of `step`, each of its
    //  parameters and locals reads what the machine has in its location, or
    //  "optimized out" where it has no location; and `b` points at a ball whose
    //  members read the bytes there.
    TEST_METHOD (StepsVariablesMatchTheMachineAtEveryStatement)
    {
        Bounce                  bounce;
        int                     step      = bounce.FindFunction ("step");
        uint32_t                entry     = 0;
        int                     call      = -1;
        int                     stops     = 0;
        int                     withValue = 0;
        auto                    callAt    = [&] (uint32_t pc)
        {
            std::vector<int>  chain = bounce.info->GetInlineChainAt (pc);

            for (int each : chain)
            {
                if (bounce.info->inlinedCalls[each].function == step)
                {
                    return each;
                }
            }

            return -1;
        };

        Assert::IsTrue (step >= 0, L"the program has step");
        Assert::IsTrue (bounce.TryRunTo ([&] (uint32_t pc) { return callAt (pc) >= 0 && bounce.GetSoftStackPointer() != 0; }), L"the program reaches step");

        call  = callAt (bounce.GetPc());
        entry = bounce.GetPc();

        //  The compiler interleaves the inlined bodies, so one call of step is
        //  one trip around main's loop, back to where step's code starts. Its
        //  locals have values only in the code that bounces the ball, so the
        //  call checked is the first that bounces it.
        for (int trip = 0; trip < kMaxTrips && withValue == 0; trip++)
        {
            stops = 0;

            for (uint64_t n = 0; n < kMaxInstructions && (n == 0 || bounce.GetPc() != entry); n++)
            {
                if (callAt (bounce.GetPc()) == call && bounce.IsStatement (bounce.GetPc()))
                {
                    withValue += CheckStepStop (bounce);
                    stops++;
                }

                bounce.machine.GetCpu()->StepOne();
            }
        }

        Logger::WriteMessage (std::format ("{} stops, {} values\n", stops, withValue).c_str());
        Assert::IsTrue (stops > 1, L"step has statements to stop at");
        Assert::IsTrue (withValue > 0, L"some variable of step has a value");
    }


    //  In `main`, each member of the ball `b` reads from its place, or
    //  "optimized out", at each of main's statements outside its inlined
    //  calls.
    TEST_METHOD (MainsBallMembersReadOneByOne)
    {
        static constexpr const char * kpszMembers[] = { "x", "y", "dx", "dy" };
        Bounce  bounce;
        int     main      = bounce.FindFunction ("main");
        int     ball      = -1;
        int     stops     = 0;
        int     withValue = 0;

        Assert::IsTrue (main >= 0, L"the program has main");

        for (int index : bounce.info->GetVariablesInScopeAt (bounce.info->functions[main].ranges[0].begin))
        {
            ball = bounce.info->variables[index].name == "b" ? index : ball;
        }

        Assert::IsTrue (ball >= 0, L"main has b");
        Assert::IsTrue (bounce.TryRunTo ([&] (uint32_t pc) { return bounce.info->FindFunctionAt (pc) == main && bounce.GetSoftStackPointer() != 0 && bounce.IsStatement (pc) &&
                                                                    bounce.info->GetInlineChainAt (pc).empty(); }), L"the program reaches main");

        for (uint64_t n = 0; stops < kMaxMainStops && n < kMaxInstructions; n++)
        {
            uint32_t  pc = bounce.GetPc();

            //  Inside an inlined call, `b` is that call's parameter.
            if (bounce.info->FindFunctionAt (pc) == main && bounce.IsStatement (pc) && bounce.info->GetInlineChainAt (pc).empty())
            {
                CWatchContext           context   (bounce.target, *bounce.info, { pc, bounce.GetSoftStackPointer() });
                CWatchEvaluator         evaluator (bounce.info, context, nullptr);
                CValueBytes             direct;
                const CType           & type      = bounce.info->types[CTypeFormatter::GetUnderlyingType (*bounce.info, bounce.info->variables[ball].type)];

                Logger::WriteMessage (std::format ("stop ${:04X}\n", pc).c_str());

                if (TryReadDirect (bounce, bounce.info->variables[ball], direct))
                {
                    for (const char * name : kpszMembers)
                    {
                        auto                     member = std::ranges::find_if (type.members, [name] (const CMember & m) { return m.name == name; });
                        std::vector<CWatchRow>   rows   = evaluator.Evaluate (std::string ("b.") + name);
                        CValueBytes              part;

                        Assert::IsTrue (member != type.members.end(), TextEncoding::NarrowToWide (name).c_str());
                        part.bytes  = { direct.bytes[member->offset] };
                        part.states = { direct.states[member->offset] };
                        Logger::WriteMessage (std::format ("  b.{} = {}\n", name, rows[0].value).c_str());
                        Assert::AreEqual (CTypeFormatter::FormatValue (*bounce.info, member->type, part, nullptr), rows[0].value, TextEncoding::NarrowToWide (name).c_str());
                        withValue += part.states[0] == CByteState::Available ? 1 : 0;
                    }
                }

                stops++;
            }

            bounce.machine.GetCpu()->StepOne();
        }

        Logger::WriteMessage (std::format ("{} stops, {} member values\n", stops, withValue).c_str());
        Assert::IsTrue (stops > 0, L"main has statements to stop at");
        Assert::IsTrue (withValue > 0, L"some member of b has a value");
    }


    //  The last stop a session reported.
    struct StopRecordingSink : NullDebugNotificationSink
    {
        StopEvent  last;

        void  OnStopped (const StopEvent & stop) override { last = stop; }
    };


    //  A debug session over a machine running an llvm-mos program from its
    //  ELF, run synchronously and stepped by source line, with the call
    //  record on from the entry point. With history, history recording starts
    //  from the entry point too, and the call record is rebuilt from it after
    //  a move, on a scratch machine whose jobs run when Drain is called.
    struct CSession
    {
        TestMachine                           machine  { "Apple2eEnhanced" };
        MachineDebugTarget                    target   { machine };
        SynchronousRunDriver                  driver   { machine, target.GetRunHook() };
        StopRecordingSink                     sink;
        DebugSession                          session  { target, sink, RunState::Paused };
        ExecutionHandlers                     execution;
        BreakpointHandlers                    breakpoints;
        RegisterHandlers                      registers;
        WatchHandlers                         watches;
        std::shared_ptr<const CDebugInfo>     info;
        std::unique_ptr<ReverseController>    controller;
        std::unique_ptr<InlineWorkQueue>      queue;
        std::unique_ptr<ScratchCallReplayer>  replayer;
        std::unique_ptr<CallStackHistory>     history;

        explicit CSession (const std::string & name, bool hasHistory = false)
        {
            FixtureProvider           fixtures;
            std::vector<Byte>         bytes;
            BinaryImage               image;
            DebugFile                 file;
            std::vector<std::string>  notes;
            std::string               error;
            ReverseSettings           settings;

            AssertSucceeded (fixtures.OpenFixture ("Debugger/LlvmMos/" + name, bytes), L"the ELF fixture is missing");
            AssertSucceeded (BinaryImageReader::Read (bytes, std::nullopt, std::nullopt, image, error), TextEncoding::NarrowToWide (error).c_str());
            AssertSucceeded (ElfDebugFileBuilder::Build (bytes, name, file, notes, error), TextEncoding::NarrowToWide (error).c_str());
            info = file.cDebugInfo;

            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            machine.GetRunner().RunCycles (kSettleCycles);

            for (const BinarySegment & segment : image.segments)
            {
                for (size_t i = 0; i < segment.bytes.size(); i++)
                {
                    machine.GetMemoryBus().WriteByte ((Word) (segment.address + i), segment.bytes[i]);
                }
            }

            machine.GetCpu()->SetPC (*image.entry);
            target.SetRunDriver (&driver);
            session.AddHandler (&execution);
            session.AddHandler (&breakpoints);
            session.AddHandler (&registers);
            session.AddHandler (&watches);
            session.GetFiles().SetDebugFile (std::move (file), L"C:\\Work\\" + TextEncoding::NarrowToWide (name));

            if (hasHistory)
            {
                controller = std::make_unique<ReverseController> (machine);
                queue      = std::make_unique<InlineWorkQueue>();
                replayer   = std::make_unique<ScratchCallReplayer>();
                history    = std::make_unique<CallStackHistory> (machine, session);

                settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles * kFramesPerKeyframe;
                AssertSucceeded (controller->Start (settings), L"Start");

                replayer->SetWorkQueue (queue.get());
                replayer->SetMachine   (machine.GetConfig(), machine.GetCurrentMachineName());
                history->Attach        (controller.get(), replayer.get());
            }

            session.GetCallRecords().SetRecording (true);
            Run ("SRC ON");
        }

        ~CSession()
        {
            if (history != nullptr)
            {
                history->Attach (nullptr, nullptr);
            }
        }

        void  Run (const std::string & line)
        {
            Reply  reply = session.ExecuteLine (line);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (line + ": " + reply.error.label).c_str());
        }

        uint32_t  GetPc()
        {
            return target.GetRegisters().pc;
        }

        //  Runs to an address the given number of times.
        void  RunTo (uint32_t address, int times = 1)
        {
            for (int i = 0; i < times; i++)
            {
                Run (std::format ("G {:04X}", address));
                Assert::AreEqual (address, GetPc(), L"the run stopped at its address");
            }
        }

        std::vector<CFrame>  GetFrames()
        {
            return CSessionWatches::GetFrames (session, session.GetCallStack());
        }

        std::vector<CWatchRow>  GetRows (const CFrame & frame)
        {
            return CSessionWatches::GetFrameRows (session, CFrameUnwinder::GetWatchFrame (frame));
        }

        //  Moves the machine through history to a position, and waits for the
        //  call record rebuilt there.
        void  SeekTo (uint64_t position)
        {
            ReverseResult  result;
            int            rounds = 0;

            history->OnMoving();
            AssertSucceeded (controller->GetSeeker().SeekToPosition (position, result), L"SeekToPosition");
            history->OnMoved (false);
            history->Service();

            do
            {
                queue->WaitAll();
                history->Service();
            }
            while (history->IsRebuilding() && ++rounds < kDrainLimit);

            Assert::IsFalse (history->IsRebuilding(), L"the rebuild finished");
        }

        //  The lowest address of a statement on a line of the function.
        uint32_t  FindStatement (std::string_view function, uint32_t line) const
        {
            uint32_t  found = UINT32_MAX;

            for (const CLineRow & row : info->lines)
            {
                int  at = info->FindFunctionAt (row.address);

                if (row.line == line && row.isStatement && !row.isEndSequence && at >= 0 && info->functions[at].name == function)
                {
                    found = (std::min) (found, row.address);
                }
            }

            Assert::AreNotEqual (UINT32_MAX, found, L"the line has a statement");
            return found;
        }
    };

    static constexpr uint64_t  kFramesPerKeyframe = 10;
    static constexpr int       kDrainLimit        = 16;
    static constexpr int       kMaxLoopStops      = 5000;
    static constexpr uint32_t  kDrawStarLine      = 97;
    static constexpr uint32_t  kSumToFirstLine    = 68;
    static constexpr uint32_t  kSumToCallLine     = 76;
    static constexpr uint32_t  kMoveCallLine      = 115;
    static constexpr int       kThirdCall         = 3;
    static constexpr const char * kpszMainLoopSteps = "Debugger/LlvmMos/main-loop-steps.txt";


    //  A stop as the reference list has it: the PC, the file and line, and
    //  the frames innermost first, an inlined one marked with `*`.
    static std::string DescribeStop (const CDebugInfo & info, uint32_t pc, const std::vector<CFrame> & frames)
    {
        int          file = -1;
        uint32_t     line = 0;
        std::string  text;

        CFrameUnwinder::TryFindLine (info, pc, file, line);
        text = std::format ("${:04X} {}:{}", pc, file >= 0 ? std::filesystem::path (info.files[file]).filename().string() : std::string ("?"), line);

        for (size_t i = 0; i < frames.size(); i++)
        {
            text += (i == 0 ? " " : " < ") + frames[i].name + (frames[i].isInlined ? "*" : "");
        }

        return text;
    }


    //  The row containing the address: a statement, its line, and how many
    //  inlined calls contain it. False for an address with no line.
    static bool TryFindRow (const CDebugInfo & info, uint32_t pc, const CLineRow * & found)
    {
        for (size_t i = 0; i + 1 < info.lines.size(); i++)
        {
            if (!info.lines[i].isEndSequence && info.lines[i].line != 0 && pc >= info.lines[i].address && pc < info.lines[i + 1].address)
            {
                found = &info.lines[i];
                return true;
            }
        }

        return false;
    }


    //  The first statement of the main loop: draw's call with '*', inlined.
    static bool IsLoopStart (const CDebugInfo & info, uint32_t pc)
    {
        const CLineRow  * row = nullptr;

        if (!TryFindRow (info, pc, row) || !row->isStatement)
        {
            return false;
        }

        for (int call : info.GetInlineChainAt (pc))
        {
            if (info.inlinedCalls[call].callLine == kDrawStarLine)
            {
                return true;
            }
        }

        return false;
    }


    //  The stops of one trip around bounce's main loop, worked out from the
    //  DWARF line table and inline entries alone: from the loop's first
    //  statement, one instruction at a time, a stop at each statement row
    //  whose line differs from the last stop's or that more inlined calls
    //  contain, until the loop's first statement comes around again.
    static std::vector<std::string> BuildMainLoopSteps (Bounce & bounce)
    {
        std::vector<std::string>  stops;
        uint32_t                  start     = 0;
        int                       lastFile  = -1;
        uint32_t                  lastLine  = 0;
        size_t                    lastDepth = 0;

        Assert::IsTrue (bounce.TryRunTo ([&] (uint32_t pc) { return IsLoopStart (*bounce.info, pc); }), L"the program runs to its loop");
        start = bounce.GetPc();

        for (uint64_t n = 0; n < kMaxInstructions && (n == 0 || bounce.GetPc() != start); n++)
        {
            uint32_t          pc    = bounce.GetPc();
            const CLineRow  * row   = nullptr;
            size_t            depth = bounce.info->GetInlineChainAt (pc).size();

            if (TryFindRow (*bounce.info, pc, row) && row->isStatement &&
                (n == 0 || row->file != lastFile || row->line != lastLine || depth > lastDepth))
            {
                stops.push_back (DescribeStop (*bounce.info, pc, CFrameUnwinder::Unwind (*bounce.info, pc, bounce.GetSoftStackPointer(), {})));
                lastFile  = row->file;
                lastLine  = row->line;
                lastDepth = depth;
            }

            bounce.machine.GetCpu()->StepOne();
        }

        return stops;
    }


    //  Writes the reference list of the main loop's stops into the fixtures.
    TEST_METHOD (OnDemand_WriteMainLoopSteps)
    {
        Bounce                    bounce;
        std::vector<std::string>  stops = BuildMainLoopSteps (bounce);
        std::filesystem::path     root  = std::filesystem::path (__FILE__).parent_path().parent_path() / "UnitTest" / "Fixtures";
        std::ofstream             out (root / kpszMainLoopSteps, std::ios::binary);

        Assert::IsTrue (stops.size() > 1, L"the loop has statements");

        for (const std::string & stop : stops)
        {
            out << stop << "\n";
        }
    }


    //  From the main loop's first statement, steps into go around the loop
    //  once and stop where the reference list does, with the same frames,
    //  inlined calls included.
    TEST_METHOD (MainLoopStepsMatchTheReferenceList)
    {
        FixtureProvider           fixtures;
        std::vector<Byte>         bytes;
        std::vector<std::string>  expected;
        std::string               text;
        std::istringstream        lines;
        std::string               line;
        CSession                  stepped ("bounce.sys.elf");
        uint32_t                  start   = 0;

        AssertSucceeded (fixtures.OpenFixture (kpszMainLoopSteps, bytes), L"the reference list is missing");
        text.assign (bytes.begin(), bytes.end());
        lines.str (text);

        while (std::getline (lines, line))
        {
            if (line.ends_with ('\r'))
            {
                line.pop_back();
            }

            if (!line.empty())
            {
                expected.push_back (line);
            }
        }

        Assert::IsTrue (expected.size() > 1, L"the reference list has stops");

        for (uint32_t pc = 0; pc <= 0xFFFF && start == 0; pc++)
        {
            start = (expected[0].starts_with (std::format ("${:04X} ", pc))) ? pc : 0;
        }

        stepped.RunTo (start);

        for (size_t i = 0; i < expected.size(); i++)
        {
            std::string  actual = DescribeStop (*stepped.info, stepped.GetPc(), stepped.GetFrames());

            Assert::AreEqual (expected[i], actual, std::format (L"stop {}", i).c_str());
            stepped.Run ("T");
        }

        Assert::AreEqual (start, stepped.GetPc(), L"around the loop once");
    }


    //  A uint8_t row's value as it reads with the given byte.
    static std::string FormatByte (const CDebugInfo & info, const CWatchRow & row, Byte value)
    {
        return CTypeFormatter::FormatValue (info, row.type, { { value }, { CByteState::Available } }, nullptr);
    }


    static const CWatchRow & FindRow (const std::vector<CWatchRow> & rows, const std::string & path)
    {
        auto  found = std::ranges::find_if (rows, [&path] (const CWatchRow & row) { return row.path == path; });

        Assert::IsTrue (found != rows.end(), TextEncoding::NarrowToWide (path).c_str());
        return *found;
    }


    static void LogFrames (CSession & s, const std::vector<CFrame> & frames)
    {
        for (const CFrame & frame : frames)
        {
            Logger::WriteMessage (std::format ("frame {} pc ${:04X} line {} rs0 {}\n", frame.name, frame.pc, frame.line,
                                               frame.softStackPointer.has_value() ? std::format ("${:04X}", *frame.softStackPointer) : std::string ("none")).c_str());

            for (const CWatchRow & row : s.GetRows (frame))
            {
                Logger::WriteMessage (std::format ("    {} = {}\n", row.path, row.value).c_str());
            }
        }
    }


    //  Stopped at the first statement of sumTo's third call, sumTo (0) called
    //  by sumTo (1): one frame for each call, each reading separate soft stack
    //  slots, and main, whose `round` is 1. Returns the frames.
    static std::vector<CFrame> CheckThirdCall (CSession & s)
    {
        std::vector<CFrame>     frames = s.GetFrames();
        std::vector<CWatchRow>  outer;
        std::vector<CWatchRow>  inner;

        LogFrames (s, frames);

        Assert::IsTrue   (frames.size() >= 3, L"two calls of sumTo and main");
        Assert::AreEqual (std::string ("sumTo"), frames[0].name);
        Assert::AreEqual (std::string ("sumTo"), frames[1].name);
        Assert::AreEqual (std::string ("main"),  frames.back().name);
        Assert::AreEqual (kSumToCallLine,        frames[1].line, L"the outer call's line is its call of itself");
        Assert::IsTrue   (frames[1].softStackPointer.has_value() && frames[0].softStackPointer.has_value());
        Assert::AreNotEqual (*frames[0].softStackPointer, *frames[1].softStackPointer, L"each call has a separate soft stack frame");

        outer = s.GetRows (frames[1]);
        Assert::AreEqual (FormatByte (*s.info, FindRow (outer, "pad[0]"), 1), FindRow (outer, "pad[0]").value, L"the outer call's n");
        Assert::AreEqual (FormatByte (*s.info, FindRow (outer, "pad[1]"), 2), FindRow (outer, "pad[1]").value);

        s.Run ("P");
        s.Run ("P");

        inner = s.GetRows (s.GetFrames()[0]);
        outer = s.GetRows (s.GetFrames()[1]);
        Assert::AreEqual (FormatByte (*s.info, FindRow (inner, "pad[0]"), 0), FindRow (inner, "pad[0]").value, L"the inner call's n, in a separate slot");
        Assert::AreEqual (FormatByte (*s.info, FindRow (inner, "pad[1]"), 1), FindRow (inner, "pad[1]").value);
        Assert::AreEqual (FormatByte (*s.info, FindRow (outer, "pad[0]"), 1), FindRow (outer, "pad[0]").value, L"the outer call's slot is as it was");

        return frames;
    }


    //  main's `round`, in an RC register at its call of sumTo, read in its
    //  frame from the registers the call stored.
    static void CheckCallersRound (CSession & s, const std::vector<CFrame> & frames)
    {
        std::vector<CWatchRow>        rows       = s.GetRows (frames.back());
        const CWatchRow             & round      = FindRow (rows, "round");
        const CLocationExpression   * expression = nullptr;

        for (int index : s.info->GetVariablesInScopeAt (frames.back().pc))
        {
            if (s.info->variables[index].name == "round")
            {
                expression = DwarfLocation::FindExpression (s.info->variables[index].location, frames.back().pc);
            }
        }

        Assert::IsNotNull (expression, L"round has a location at the call");
        Assert::IsTrue    (expression->pieces.size() == 1 && expression->pieces[0].kind == CPieceKind::Register, L"round is in a register at the call");
        Assert::AreEqual  (FormatByte (*s.info, round, 1), round.value, L"main's round");
    }


    //  The third call of the recursive sumTo, its frames and their locals; a
    //  step out to its caller; and a step over a call in main.
    TEST_METHOD (CallsFramesStepOverAndStepOut)
    {
        CSession             s ("calls.sys.elf");
        std::vector<CFrame>  frames;
        std::vector<CFrame>  after;
        uint32_t             moveCall = s.FindStatement ("main", kMoveCallLine);
        uint16_t             count    = 0;

        s.RunTo (s.FindStatement ("sumTo", kSumToFirstLine), kThirdCall);
        frames = CheckThirdCall (s);
        CheckCallersRound (s, frames);

        s.Run ("RTS");
        after = s.GetFrames();
        LogFrames (s, after);
        Assert::AreEqual (std::string ("sumTo"), after[0].name, L"back in the outer call");
        Assert::AreEqual (frames.size() - 1, after.size(), L"one frame fewer");
        Assert::AreEqual (kSumToCallLine, after[0].line);

        s.RunTo (moveCall);
        count = (uint16_t) std::stoi (CSessionWatches::Evaluate (s.session, "count")[0].value);
        s.Run ("P");
        after = s.GetFrames();
        Assert::AreEqual (std::string ("main"), after.back().name);
        Assert::AreNotEqual (kMoveCallLine, after[0].line, L"past the call of move");
        Assert::IsTrue (after[0].name != "move", L"not inside move");
        Assert::AreEqual ((uint16_t) (count + 1), (uint16_t) std::stoi (CSessionWatches::Evaluate (s.session, "count")[0].value), L"move ran");
    }


    //  The same third call, after a move back through history
    //  after the program ran on: the call record rebuilt from history has
    //  the same frames, RS0s, and locals, and a step out stops where it did.
    TEST_METHOD (CallsFramesAtAPastPoint)
    {
        CSession             s ("calls.sys.elf", true);
        uint32_t             first    = s.FindStatement ("sumTo", kSumToFirstLine);
        uint64_t             position = 0;
        std::vector<CFrame>  live;
        std::vector<CFrame>  past;

        s.RunTo (first, kThirdCall);
        position = s.machine.GetRunner().GetPosition();
        live     = s.GetFrames();

        s.RunTo (first, kThirdCall);
        s.SeekTo (position);

        Assert::AreEqual (first, s.GetPc(), L"back at the third call");
        past = CheckThirdCall (s);
        Assert::AreEqual (live.size(), past.size());

        for (size_t i = 0; i < live.size(); i++)
        {
            Assert::AreEqual (live[i].name, past[i].name);
            Assert::IsTrue   (live[i].softStackPointer == past[i].softStackPointer, std::format (L"frame {}'s RS0", i).c_str());
        }

        CheckCallersRound (s, past);

        s.Run ("RTS");
        Assert::AreEqual (std::string ("sumTo"), s.GetFrames()[0].name);
        Assert::AreEqual (kSumToCallLine, s.GetFrames()[0].line);
    }


    //  The statements of a line of the inlined `step`, lowest address
    //  first.
    static std::vector<uint32_t> FindStepStatements (const CSession & s, uint32_t line)
    {
        std::vector<uint32_t>  found;

        for (const CLineRow & row : s.info->lines)
        {
            std::vector<int>  chain = s.info->GetInlineChainAt (row.address);

            if (row.line == line && row.isStatement && !row.isEndSequence &&
                std::ranges::any_of (chain, [&s] (int call) { return s.info->functions[s.info->inlinedCalls[call].function].name == "step"; }))
            {
                found.push_back (row.address);
            }
        }

        std::ranges::sort (found);
        return found;
    }


    static std::string ReadWatch (CSession & s, const std::string & text)
    {
        std::vector<CWatchRow>  rows = CSessionWatches::Evaluate (s.session, text);

        Assert::IsFalse (rows.empty(), TextEncoding::NarrowToWide (text).c_str());
        Assert::IsFalse (rows[0].isError, TextEncoding::NarrowToWide (text + ": " + rows[0].value).c_str());
        return rows[0].value;
    }


    //  A breakpoint on the line of the inlined `step` that turns the ball
    //  around at the top or the bottom. `b` is optimized out everywhere in
    //  `step`'s code, so the conditions read the global `bounces`. A C
    //  condition's numbers are decimal: `bounces >= 10` stops first with
    //  `bounces` from 10 to 15, where 035's hex would need 16. A condition
    //  that can't be evaluated stops at the next pass, with the reason in
    //  the console.
    TEST_METHOD (CConditionStopsOnlyWhenTrue)
    {
        static constexpr uint32_t  kTurnYLine  = 47;
        static constexpr int       kThreshold  = 10;
        static constexpr int       kHexTen     = 0x10;
        CSession                   s ("bounce.sys.elf");
        std::vector<uint32_t>      candidates  = FindStepStatements (s, kTurnYLine);
        uint32_t                   at          = 0;
        int                        bounces     = 0;
        std::string                console;



        Assert::IsFalse (candidates.empty(), L"step's line that turns the ball around has a statement");
        at = candidates[0];

        s.Run (std::format ("BP {:04X}", at));
        s.Run ("G");
        Assert::AreEqual (at, s.GetPc(), L"the unconditional breakpoint stopped");
        Assert::IsTrue   (std::stoi (ReadWatch (s, "bounces")) < kThreshold, L"the first turn comes before 10 bounces");
        Assert::AreEqual (std::string ("0"), ReadWatch (s, "bounces >= 10"));

        s.Run ("BPC *");
        s.Run (std::format ("BP {:04X} IF bounces >= 10", at));
        s.Run ("G");
        bounces = std::stoi (ReadWatch (s, "bounces"));
        Assert::AreEqual (at, s.GetPc(), L"the conditional breakpoint stopped");
        Assert::IsTrue   (bounces >= kThreshold && bounces < kHexTen, std::format (L"bounces {} is read as decimal", bounces).c_str());
        Assert::AreEqual (std::string ("1"), ReadWatch (s, "bounces >= 10"));
        Assert::IsTrue   (s.sink.last.conditionError.empty());

        s.Run ("BPC *");
        s.Run (std::format ("BP {:04X} IF b->y == 23 && b->dy > 0", at));
        s.Run ("G");
        console = AppleWinFormatter::FormatStop (s.sink.last);
        Assert::AreEqual (at, s.GetPc(), L"a condition that can't be evaluated stops");
        Assert::AreEqual (std::string (CTypeFormatter::kpszOptimizedOut), s.sink.last.conditionError);
        Assert::IsTrue   (console.find ("if b->y == 23 && b->dy > 0, which can't be evaluated: <optimized out>") != std::string::npos, TextEncoding::NarrowToWide (console).c_str());
    }


    //  Stopped in the third call of the recursive sumTo: the Soft stack has rows
    //  for each C frame, with its function, of the bytes memory has, and RC0-RC31
    //  and RS0-RS15 read what the zero page has.
    TEST_METHOD (SoftStackRowsAndRegistersMatchMemory)
    {
        CSession                     s ("calls.sys.elf");
        std::vector<CFrame>          frames;
        std::vector<CSoftStackLine>  lines;
        Reply                        reply;
        size_t                       starts   = 0;
        size_t                       rows     = 0;
        Word                         rc0      = s.info->registerMap.GetRc0();

        s.RunTo (s.FindStatement ("sumTo", kSumToFirstLine), kThirdCall);

        frames = s.GetFrames();
        lines  = CSessionWatches::GetSoftStack (s.session, frames);

        Assert::IsFalse (lines.empty());

        for (const CSoftStackLine & line : lines)
        {
            Byte  first = 0;

            starts += line.isRepeat ? 0 : 1;

            Assert::IsTrue (s.session.TryPeek (line.address, first));
            Assert::IsTrue (line.bytes.starts_with (std::format ("{:02X}", first)), L"a row begins with the byte memory has");
            rows++;
        }

        Assert::IsTrue   (starts >= 3, L"two calls of sumTo and main");
        Assert::IsTrue   (rows > 0);
        Assert::AreEqual (std::string ("sumTo"), lines[0].function);

        reply = s.session.ExecuteLine ("R");

        Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (reply.error.label + ": " + reply.error.detail).c_str());
        Assert::IsTrue (std::holds_alternative<RegistersData> (reply.data));

        const RegistersData & data = std::get<RegistersData> (reply.data);

        Assert::IsTrue (data.softRegisters.has_value());

        for (size_t i = 0; i < CSoftRegisters::kRcCount; i++)
        {
            Byte  value = 0;

            Assert::IsTrue   (s.session.TryPeek ((Word) (rc0 + i), value));
            Assert::AreEqual (value, data.softRegisters->at (i), std::format (L"RC{}", i).c_str());
        }

        Word  rs0 = 0;

        Assert::IsTrue   (s.session.TryGetRegister ("RS0", rs0));
        Assert::AreEqual (CSoftRegisters::GetPair (*data.softRegisters, 0), rs0);
        Assert::AreEqual (*frames[0].softStackPointer, rs0, L"RS0 is the innermost frame's soft stack pointer");
    }


    //  The cc65 build of the demo: its debug file, with csym records, loaded
    //  by the console's own command. The reply ends with the notice, the
    //  infobar for the loaded file is due once and has its two buttons in the
    //  tab order, and the file still gives source lines.
    TEST_METHOD (Cc65BounceDebugFileLoadsWithTheNoticeAndSourceLines)
    {
        FixtureProvider      fixtures;
        TestMachine          machine      { "Apple2eEnhanced" };
        MachineDebugTarget   target       { machine };
        StopRecordingSink    sink;
        InMemoryFileSystem   files;
        DebugSession         session      { target, sink, RunState::Paused };
        SymbolHandlers       handlers;
        std::vector<Byte>    bytes;
        Reply                reply;
        MockCc65NoticePrefs  prefs;
        DxuiPanel            panel;
        int                  changedCount = 0;
        Cc65NoticeInfobar    infobar      { panel, [&changedCount] { changedCount++; } };
        DxuiFocusManager     focus;
        DxuiDpiScaler        scaler;
        std::wstring         path         = L"C:\\Work\\bounce.dbg";



        AssertSucceeded (fixtures.OpenFixture ("Debugger/Cc65C/bounce.dbg", bytes), L"the debug file fixture is missing");
        Assert::IsFalse (bytes.empty(), L"the debug file fixture has bytes");

        session.AddHandler (&handlers);
        session.GetHostFiles().SetFileSystem (&files);
        session.GetHostFiles().SetCurrentDirectory (L"C:\\Work");
        files.WriteAllText (path, std::string ((const char *) bytes.data(), bytes.size()));

        reply = session.ExecuteLine ("SYMUSER LOAD \"bounce.dbg\"");
        session.FormatReply (reply);

        Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (reply.error.label + ", " + reply.error.detail).c_str());
        Assert::IsTrue   (reply.text.size() >= 2, L"the load line, then the notice");
        Assert::IsTrue   (reply.text.front().starts_with ("Loaded "), L"the load line first");
        Assert::AreEqual (Cc65Notice::GetText ("bounce.dbg"), reply.text.back(), L"the notice is the last line");

        Assert::IsTrue (session.GetFiles().HasDebugFile());
        Assert::IsTrue (session.GetFiles().GetDebugFile().hasCSymbols, L"bounce.dbg has csym records");
        Assert::IsTrue (session.GetFiles().HasSourceLines(),           L"source lines still load");

        //  A C line, not the generated assembly's, and the C names.
        std::string  sourceFile;
        int          sourceLine = 0;
        Word         address    = 0;

        Assert::IsTrue   (session.GetFiles().TryGetSourceLine (0x0970, sourceFile, sourceLine));
        Assert::AreEqual (std::string ("bounce.c"), sourceFile);
        Assert::AreEqual (56, sourceLine);
        Assert::IsTrue   (session.TryResolveSymbol ("main", address));
        Assert::AreEqual ((Word) 0x0951, address);
        Assert::IsTrue   (session.TryResolveSymbol ("draw", address));
        Assert::AreEqual ((Word) 0x0823, address, L"the program's draw, not the ROM's DRAW");
        Assert::IsTrue   (session.TryResolveSymbol ("bounces", address), L"a global");
        Assert::AreEqual ((Word) 0x12A5, address);

        //  The same load again has the notice again, as every load does.
        reply = session.ExecuteLine ("SYMUSER LOAD \"bounce.dbg\"");
        session.FormatReply (reply);
        Assert::AreEqual (Cc65Notice::GetText ("bounce.dbg"), reply.text.back(), L"the notice comes with every load");

        //  The infobar for that file: due once, with Don't show again and the
        //  close button reachable by Tab, in that order.
        focus.SetRowEpsilonDip (32.0f);
        focus.Attach (&panel);

        Assert::IsTrue  (infobar.Apply (&prefs, path, session.GetFiles().GetDebugFile().hasCSymbols));
        Assert::IsTrue  (infobar.Apply (&prefs, L"", false), L"unloading takes it down");
        Assert::IsFalse (infobar.Apply (&prefs, path, true), L"the same path is not due again");
        Assert::IsTrue  (infobar.Apply (&prefs, L"C:\\Other\\bounce.dbg", true), L"another path is");

        infobar.Place (RECT { 0, 0, 1200, 600 }, scaler);
        focus.Rebuild();

        Assert::AreEqual ((size_t) 2, focus.GetTabOrderCount(), L"two buttons in the tab order");
        Assert::AreEqual (static_cast<void *> (infobar.GetHideButton()),  static_cast<void *> (focus.GetTabOrderAt (0)));
        Assert::AreEqual (static_cast<void *> (infobar.GetCloseButton()), static_cast<void *> (focus.GetTabOrderAt (1)));
    }


    //  The milliseconds a call takes.
    static double MeasureMilliseconds (const std::function<void()> & body)
    {
        std::chrono::steady_clock::time_point  start = std::chrono::steady_clock::now();

        body();

        return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
    }


    static constexpr double    kMaxLoadMilliseconds = 1000.0;
    static constexpr double    kMaxStopMilliseconds = 50.0;
    static constexpr int       kWatchCount          = 20;
    static constexpr int       kStopSamples         = 5;
    static constexpr uint32_t  kTurnLine            = 47;


    //  The demo's ELF reads into an image and its C debug info in well under
    //  a second, and after a stop, the watch list of twenty C watches and the
    //  frame's Locals, Soft stack, and tips are rebuilt in under 50
    //  milliseconds. The median of several stops is the time.
    TEST_METHOD (TheDemoLoadsInUnderASecondAndAStopWithTwentyCWatchesUpdatesInUnderFiftyMilliseconds)
    {
        static constexpr const char * kpszWatches[] = { "bounces", "bounces + 1", "rowBase[3]", "bounces > 3", "rowBase[23] * 2" };
        FixtureProvider           fixtures;
        std::vector<Byte>         bytes;
        BinaryImage               image;
        DebugFile                 file;
        std::vector<std::string>  notes;
        std::string               error;
        double                    loadMs  = 0.0;
        std::vector<double>       stopMs;



        AssertSucceeded (fixtures.OpenFixture ("Debugger/LlvmMos/bounce.sys.elf", bytes), L"the ELF fixture is missing");

        loadMs = MeasureMilliseconds ([&]
        {
            AssertSucceeded (BinaryImageReader::Read (bytes, std::nullopt, std::nullopt, image, error), TextEncoding::NarrowToWide (error).c_str());
            AssertSucceeded (ElfDebugFileBuilder::Build (bytes, "bounce.sys.elf", file, notes, error), TextEncoding::NarrowToWide (error).c_str());
        });

        Logger::WriteMessage (std::format ("ELF load: {:.1f} ms\n", loadMs).c_str());
        Assert::IsNotNull (file.cDebugInfo.get(), L"the ELF has C debug info");
        Assert::IsTrue    (loadMs < kMaxLoadMilliseconds, std::format (L"the load took {:.1f} ms", loadMs).c_str());

        std::unique_ptr<CSession>  s = std::make_unique<CSession> ("bounce.sys.elf");

        for (int i = 0; i < kWatchCount; i++)
        {
            s->Run (std::format ("W EXPR {}", kpszWatches[i % std::size (kpszWatches)]));
        }

        s->Run (std::format ("BP {:04X}", FindStepStatements (*s, kTurnLine)[0]));

        for (int sample = 0; sample < kStopSamples; sample++)
        {
            Reply                  list;
            DebuggerViewSnapshot   snapshot;
            double                 elapsed = 0.0;

            s->Run ("G");

            elapsed = MeasureMilliseconds ([&]
            {
                list               = s->session.ExecuteLine ("WL");
                snapshot.callStack = s->session.GetCallStack();
                AutoWatchBuilder().BuildCWatches (s->session, 0, snapshot);
            });

            Assert::AreEqual ((int) CommandStatus::Ok, (int) list.status, L"WL");
            Assert::AreEqual ((size_t) kWatchCount, std::get<WatchListData> (list.data).entries.size(), L"every watch is listed");

            for (const WatchEntry & entry : std::get<WatchListData> (list.data).entries)
            {
                Assert::IsFalse (entry.cRows.empty(), TextEncoding::NarrowToWide (entry.expression).c_str());
                Assert::IsFalse (entry.cRows[0].isError, TextEncoding::NarrowToWide (entry.expression + ": " + entry.cRows[0].value).c_str());
            }

            Assert::IsFalse (snapshot.cFrames.empty(), L"the frame's rows were built");
            stopMs.push_back (elapsed);
            Logger::WriteMessage (std::format ("stop {}: {:.2f} ms\n", sample, elapsed).c_str());
        }

        std::ranges::sort (stopMs);
        Logger::WriteMessage (std::format ("median stop: {:.2f} ms\n", stopMs[stopMs.size() / 2]).c_str());
        Assert::IsTrue (stopMs[stopMs.size() / 2] < kMaxStopMilliseconds, std::format (L"the median stop took {:.2f} ms", stopMs[stopMs.size() / 2]).c_str());
    }


    //  Breakpoints on a line of `move`. With no condition the first call
    //  stops. With `p->x == 15`, only
    //  the fifth call stops, and the values read there are the ones the
    //  condition tested.
    TEST_METHOD (AConditionOnAStructMemberInMoveStopsOnlyWhenTrue)
    {
        static constexpr uint32_t  kStoreYLine   = 60;
        static constexpr int       kFirstX       = 11;
        static constexpr int       kTargetX      = 15;
        static constexpr int       kTargetY      = 6;
        static constexpr int       kCallsBefore  = 4;
        CSession                   s ("calls.sys.elf");
        uint32_t                   at            = s.FindStatement ("move", kStoreYLine);



        s.Run (std::format ("BP {:04X}", at));
        s.Run ("G");
        Assert::AreEqual (at, s.GetPc(), L"the unconditional breakpoint stopped");
        Assert::AreEqual (std::to_string (kFirstX), ReadWatch (s, "p->x"), L"on the first call p->x is not 15");
        Assert::AreEqual (std::string ("0"), ReadWatch (s, "p->x == 15"));

        s.Run ("BPC *");
        s.Run (std::format ("BP {:04X} IF p->x == {}", at, kTargetX));
        s.Run ("G");

        Assert::AreEqual (at, s.GetPc(), L"the conditional breakpoint stopped");
        Assert::IsTrue   (s.sink.last.conditionError.empty(), TextEncoding::NarrowToWide (s.sink.last.conditionError).c_str());
        Assert::AreEqual (std::to_string (kTargetX), ReadWatch (s, "p->x"), L"stopped with p->x as tested");
        Assert::AreEqual (std::to_string (kTargetY), ReadWatch (s, "p->y"));
        Assert::AreEqual (std::string ("1"), ReadWatch (s, "p->x == 15"));
        Assert::AreEqual (std::to_string (kCallsBefore), ReadWatch (s, "count"), L"it stopped on the fifth call, not an earlier one");
    }


    //  A debug session that loads an ELF the way the console's BLOAD does:
    //  from a file system, the program's source beside it, and the PC at its
    //  entry point.
    struct BloadSession
    {
        TestMachine                           machine  { "Apple2eEnhanced" };
        MachineDebugTarget                    target   { machine };
        SynchronousRunDriver                  driver   { machine, target.GetRunHook() };
        StopRecordingSink                     sink;
        DebugSession                          session  { target, sink, RunState::Paused };
        InMemoryFileSystem                    files;
        ExecutionHandlers                     execution;
        BreakpointHandlers                    breakpoints;
        RegisterHandlers                      registers;
        WatchHandlers                         watches;
        MemoryHandlers                        memory;
        SymbolHandlers                        symbols;

        //  The window's state and builder, from stop to stop, so the Auto rows
        //  have what the statement at the stop before assigned.
        std::unique_ptr<DebuggerViewState>    viewState   = std::make_unique<DebuggerViewState>();
        std::unique_ptr<DebugViewBuilder>     viewBuilder = std::make_unique<DebugViewBuilder>();

        BloadSession (const std::string & name, const std::string & sourceName)
        {
            FixtureProvider    fixtures;
            std::vector<Byte>  elf;
            std::vector<Byte>  source;

            AssertSucceeded (fixtures.OpenFixture ("Debugger/LlvmMos/" + name, elf), L"the ELF fixture is missing");
            AssertSucceeded (fixtures.OpenFixture ("Debugger/LlvmMos/" + sourceName, source), L"the source fixture is missing");
            files.WriteAllText (L"C:\\Work\\" + TextEncoding::NarrowToWide (name), std::string ((const char *) elf.data(), elf.size()));
            files.WriteAllText (L"C:\\Work\\" + TextEncoding::NarrowToWide (sourceName), std::string ((const char *) source.data(), source.size()));

            machine.PowerCycle();
            GuestSession::StartFromPowerOn (machine);
            machine.GetRunner().RunCycles (kSettleCycles);

            target.SetRunDriver (&driver);
            session.GetHostFiles().SetFileSystem (&files);
            session.AddHandler (&execution);
            session.AddHandler (&breakpoints);
            session.AddHandler (&registers);
            session.AddHandler (&watches);
            session.AddHandler (&memory);
            session.AddHandler (&symbols);
            session.GetCallRecords().SetRecording (true);

            Run ("BLOAD C:\\Work\\" + name);
        }

        void  Run (const std::string & line)
        {
            Reply  reply = session.ExecuteLine (line);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (line + ": " + reply.error.label + " " + reply.error.detail).c_str());
        }

        //  The Auto rows at the current stop, as `label=value` separated by
        //  spaces, built as the window builds them: from a capture of the
        //  machine and a view of the session, on a session of the builder's.
        std::string  GetAutoText()
        {
            std::unique_ptr<DebuggerViewSnapshot>  snapshot = GetSnapshot();
            std::string                            text;



            for (const DebuggerViewSnapshot::CAutoWatch & watch : snapshot->cAutoWatches)
            {
                text += std::format ("{}{}={} ", watch.isPrevious ? "*" : "", watch.key, watch.rows[0].value);
            }

            return text;
        }

        //  The snapshot the window builds at the current stop.
        std::unique_ptr<DebuggerViewSnapshot>  GetSnapshot()
        {
            std::shared_ptr<DebugViewCapture>      capture  = std::make_shared<DebugViewCapture>();
            std::unique_ptr<DebuggerViewSnapshot>  snapshot = std::make_unique<DebuggerViewSnapshot>();
            DebugViewInput                         input;



            DebugViewCapture::Take (target, CallRecord(), 0, 0, *capture);
            session.TakeView (input.session);

            input.capture  = capture;
            input.isPaused = true;
            *snapshot      = viewBuilder->Build (*viewState, input);

            return snapshot;
        }
    };


    //  An llvm-mos ELF loaded by BLOAD steps by source statement, with the PC
    //  at its entry point.
    TEST_METHOD (BloadOfAnElfTurnsOnSourceStepping)
    {
        BloadSession  s ("calls.sys.elf", "calls.c");



        Assert::IsTrue (s.session.GetFiles().IsStepBySource(), L"a C program steps by source");
    }


    //  Inside `move`, `p` points at a ball, and the tip over `p->x` is the
    //  tip of that member.
    TEST_METHOD (AMemberOfAPointerHasATipOfItsOwnAtAStop)
    {
        BloadSession                           s ("calls.sys.elf", "calls.c");
        std::unique_ptr<DebuggerViewSnapshot>  snapshot;
        std::string                            tip;



        s.Run ("BP calls.c:59");
        s.Run ("G");
        snapshot = s.GetSnapshot();
        tip      = CVariableTips::GetTip (*snapshot, 0, 59, "p->x");

        Assert::IsFalse (snapshot->cFrameTips.empty(), L"the stop has frames");
        Assert::IsTrue  (tip.find ("p->x = ") != std::string::npos, TextEncoding::NarrowToWide ("tip: " + tip).c_str());
    }


    //  The Auto labels at a stop in order, a name the previous statement
    //  assigned with a `*` before it.
    static std::string  GetAutoLabelsAt (BloadSession & s, uint32_t line)
    {
        std::string  text;
        std::string  labels;
        size_t       at = 0;



        s.Run ("BPC *");
        s.Run (std::format ("BP calls.c:{}", line));
        s.Run ("G");
        text = s.GetAutoText();

        while (at < text.size())
        {
            size_t  space = text.find (' ', at);
            size_t  equal = text.find ('=', at);



            labels += text.substr (at, equal - at) + " ";
            at      = (space == std::string::npos) ? text.size() : space + 1;
        }

        return labels;
    }


    //  The Autos of `p->x = nx;` have the line's variables, a member as a
    //  row after its variable, and what the statement above it assigned.
    TEST_METHOD (AutosOfAnAssignmentListTheLinesMembersAndThePreviousAssignment)
    {
        BloadSession  s ("calls.sys.elf", "calls.c");



        Assert::AreEqual (std::string ("p p->x nx *ny "), GetAutoLabelsAt (s, 59));
    }


    //  `p->y = ny;` has p, p->y and ny, and not nx, which the line above it
    //  only read. p is marked, and p->x is a row of its own, as that line
    //  assigned p->x.
    TEST_METHOD (AutosListWhatThePreviousStatementAssignedAndNotWhatItRead)
    {
        BloadSession  s ("calls.sys.elf", "calls.c");



        Assert::AreEqual (std::string ("*p p->y ny *p->x "), GetAutoLabelsAt (s, 60));
    }


    //  `++count;` has the global `count`, and p, marked, as the line above it
    //  assigned p->y, then p->y as a row of its own.
    TEST_METHOD (AutosListAGlobalAndTheBaseOfAnAssignedMember)
    {
        BloadSession  s ("calls.sys.elf", "calls.c");



        Assert::AreEqual (std::string ("count *p *p->y "), GetAutoLabelsAt (s, 61));
    }


    //  Back at the inner loop's header from its body, Autos have col, gGrid
    //  marked with the rows down to the element the body wrote, and that
    //  element as a row of its own.
    TEST_METHOD (AutosListTheArrayOfTheElementTheLoopBodyAssigned)
    {
        BloadSession                           s ("calls.sys.elf", "calls.c");
        std::unique_ptr<DebuggerViewSnapshot>  snapshot;



        GetAutoLabelsAt (s, 111);
        GetAutoLabelsAt (s, 109);

        snapshot = s.GetSnapshot();
        Assert::AreEqual ((size_t) 3, snapshot->cAutoWatches.size(), L"col, gGrid and the element");
        Assert::AreEqual (std::string ("col"),   snapshot->cAutoWatches[0].key);
        Assert::AreEqual (std::string ("gGrid"), snapshot->cAutoWatches[1].key);
        Assert::AreEqual (std::string ("gGrid[0][0]"), snapshot->cAutoWatches[2].key, L"the element of the first pass, r and col as they were then");
        Assert::IsTrue   (snapshot->cAutoWatches[1].isPrevious && snapshot->cAutoWatches[2].isPrevious && !snapshot->cAutoWatches[0].isPrevious);
        Assert::IsTrue ((std::set<std::string> { "gGrid", "gGrid[0]", "gGrid[0][0]" }) == snapshot->cAutoWatches[1].assignedPaths);
        Assert::IsTrue ((std::set<std::string> { "gGrid[0][0]" }) == snapshot->cAutoWatches[2].assignedPaths);
    }


    //  An ELF loaded as BLOAD does lists the variables of an open line in
    //  the Auto rows.
    TEST_METHOD (AutosOfABloadedProgramListTheVariablesOfTheLine)
    {
        static constexpr uint32_t  kMoveLine   = 59;
        static constexpr uint32_t  kSumToLine  = 76;
        BloadSession               s ("calls.sys.elf", "calls.c");
        std::string                autos;



        s.Run (std::format ("BP calls.c:{}", kMoveLine));
        s.Run ("G");
        autos = s.GetAutoText();
        Assert::IsTrue (autos.find ("p=") != std::string::npos, TextEncoding::NarrowToWide ("move line 59: " + autos).c_str());

        s.Run ("BPC *");
        s.Run (std::format ("BP calls.c:{}", kSumToLine));
        s.Run ("G");
        autos = s.GetAutoText();
        Assert::IsTrue (autos.find ("rest=") != std::string::npos && autos.find ("n=") != std::string::npos, TextEncoding::NarrowToWide ("sumTo line 76: " + autos).c_str());
    }
};
