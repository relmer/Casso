#include "Pch.h"

#include "FixtureProvider.h"
#include "GuestSession.h"
#include "HResultAssert.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Debugger/BinaryImageReader.h"
#include "Debugger/CDebug/ElfImage.h"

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
};
