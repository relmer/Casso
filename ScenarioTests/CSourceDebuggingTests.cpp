#include "Pch.h"

#include "FixtureProvider.h"
#include "GuestSession.h"
#include "HResultAssert.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Debugger/BinaryImageReader.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/DwarfLocation.h"
#include "Debugger/CDebug/ElfDebugFileBuilder.h"
#include "Debugger/CDebug/ElfImage.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CWatchEvaluator.h"
#include "Debugger/CDebug/ICLocationContext.h"
#include "Debugger/MachineDebugTarget.h"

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
};
