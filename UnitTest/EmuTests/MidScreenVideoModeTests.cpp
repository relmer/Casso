#include "Pch.h"

#include "TestMachine.h"
#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"
#include "Video/VideoFrameComposer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

using Table = ScanlineSwitchTable;





////////////////////////////////////////////////////////////////////////////////
//
//  MidScreenVideoModeTests
//
//  6502 programs that change display switches partway down the screen, and the
//  state the machine's scanline table has for each line.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MidScreenVideoModeTests)
{
public:

    //  The program changes modes at eight evenly spaced lines, timed from the
    //  end of vertical blanking.
    TEST_METHOD (EightModesDownTheScreen_IIe)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);



        LoadBands (machine);

        machine.GetRunner().RunCycles (static_cast<uint64_t> (kFrames) * VideoTiming::kCyclesPerFrame);
        VideoFrameComposer::AdvanceToBeam (machine);

        for (int line = 0; line < Table::kLineCount; line++)
        {
            Assert::AreEqual (kStates[line / kBandLines], machine.GetScanlineSwitches().GetLineState (line), std::format (L"line {}", line).c_str());
        }
    }


    TEST_METHOD (AStateSavedMidFrame_LoadsEveryLinesMode)
    {
        constexpr uint64_t  kMidFrame  = VideoTiming::kCyclesPerFrame / 2;
        constexpr uint64_t  kRunCycles = static_cast<uint64_t> (kFrames) * VideoTiming::kCyclesPerFrame + kMidFrame;
        constexpr uint64_t  kMoreLines = 40 * kCyclesPerLine;

        auto               source = std::make_unique<TestMachine> ("Apple2e", TestMachine::Slots::Empty);     // heap: two machines overflow the frame (C6262)
        auto               target = std::make_unique<TestMachine> ("Apple2e", TestMachine::Slots::Empty);
        std::vector<Byte>  state;



        LoadBands (*source);
        source->GetRunner().RunCycles (kRunCycles);

        state = Save (*source);
        VideoFrameComposer::AdvanceToBeam (*source);

        Assert::IsFalse (source->GetScanlineSwitches().IsUniform(), L"the screen has more than one mode");
        Assert::IsTrue  (state == Save (*source), L"drawing a frame doesn't change the saved bytes");

        Load (*target, state);
        CheckSameLines (*source, *target);

        VideoFrameComposer::AdvanceToBeam (*target);
        CheckSameLines (*source, *target);

        source->GetRunner().RunCycles (kMoreLines);
        target->GetRunner().RunCycles (kMoreLines);
        VideoFrameComposer::AdvanceToBeam (*source);
        VideoFrameComposer::AdvanceToBeam (*target);
        CheckSameLines (*source, *target);
    }


    TEST_METHOD (GraphicsThenText_IIPlus)
    {
        CheckTwoChanges ("Apple2Plus", 0xC050, 0xC051, Table::kGraphics);
    }


    TEST_METHOD (EightyColumnsThenForty_IIc)
    {
        CheckTwoChanges ("Apple2c", 0xC00D, 0xC00C, Table::k80Col);
    }


private:

    static constexpr uint32_t  kCyclesPerLine = 65;
    static constexpr int       kFrames        = 4;
    static constexpr int       kBandLines     = 24;
    static constexpr int       kBandCount     = 8;

    static constexpr Byte  kStates[kBandCount] =
    {
        Table::k80Col,
        0,
        Table::kGraphics,
        Table::kGraphics | Table::k80Col | Table::kDoubleHires,
        Table::kGraphics,
        Table::kGraphics | Table::kHires,
        Table::kGraphics | Table::kHires,
        Table::kGraphics | Table::kHires | Table::k80Col | Table::kDoubleHires,
    };


    //  Machine code at $6000, clear of every display page.
    struct Program
    {
        static constexpr Word  kOrigin = 0x6000;

        std::vector<Byte>  code;


        Word GetAddress() const
        {
            return static_cast<Word> (kOrigin + code.size());
        }


        void Emit (std::initializer_list<Byte> bytes)
        {
            code.insert (code.end(), bytes);
        }


        void Store (Word address)
        {
            Emit ({ 0x8D, static_cast<Byte> (address & 0xFF), static_cast<Byte> (address >> 8) });      // STA, 4 cycles
        }


        void Branch (Byte opcode, Word target)
        {
            Emit ({ opcode, static_cast<Byte> (target - (GetAddress() + 2)) });
        }


        void Jump (Word target)
        {
            Emit ({ 0x4C, static_cast<Byte> (target & 0xFF), static_cast<Byte> (target >> 8) });
        }


        //  Exactly `cycles` cycles, which may not be 1. A loop of n passes
        //  takes 5n + 1, and one more per pass if its branch crosses a page.
        void Delay (uint32_t cycles)
        {
            constexpr uint32_t  kPassCycles   = 5;
            constexpr uint32_t  kMaxPasses    = 250;
            constexpr uint32_t  kSmallestLoop = 11;
            constexpr int       kLoopBytes    = 5;



            while (cycles >= kSmallestLoop)
            {
                uint32_t  passes = std::min ((cycles - 3) / kPassCycles, kMaxPasses);
                Word      loop   = static_cast<Word> (GetAddress() + 2);

                if ((loop >> 8) != ((GetAddress() + kLoopBytes) >> 8))
                {
                    Emit ({ 0xEA });                                    // NOP, 2 cycles
                    cycles -= 2;
                    continue;
                }

                Emit   ({ 0xA2, static_cast<Byte> (passes), 0xCA });    // LDX #n, DEX
                Branch (0xD0, loop);                                    // BNE
                cycles -= kPassCycles * passes + 1;
            }

            Assert::AreNotEqual (1u, cycles, L"no instruction takes one cycle");

            if (cycles % 2 != 0)
            {
                Emit ({ 0x24, 0x00 });                                  // BIT $00, 3 cycles
                cycles -= 3;
            }

            for (; cycles > 0; cycles -= 2)
            {
                Emit ({ 0xEA });
            }
        }


        void Load (TestMachine & machine) const
        {
            MemoryBus  & bus = machine.GetMemoryBus();



            // On the //e, a display switch has the MMU page main RAM in;
            // before that, the pages map to the CPU's array.
            bus.ReadByte (0xC054);

            for (size_t index = 0; index < code.size(); index++)
            {
                bus.WriteByte (static_cast<Word> (kOrigin + index), code[index]);
            }

            machine.GetCpu()->SetPC (kOrigin);
        }
    };


    //  Stores that set the switches to a state. Returns the rest of `cycles`.
    static uint32_t EmitSwitches (Program & program, Byte state, uint32_t cycles = 0)
    {
        constexpr uint32_t  kStoreCycles = 4;
        const Word          addresses[]  =
        {
            static_cast<Word> ((state & Table::kGraphics)    != 0 ? 0xC050 : 0xC051),
            static_cast<Word> ((state & Table::kHires)       != 0 ? 0xC057 : 0xC056),
            static_cast<Word> ((state & Table::k80Col)       != 0 ? 0xC00D : 0xC00C),
            static_cast<Word> ((state & Table::kDoubleHires) != 0 ? 0xC05E : 0xC05F),
        };



        for (Word address : addresses)
        {
            program.Store (address);
        }

        return cycles - std::min (cycles, kStoreCycles * static_cast<uint32_t> (std::size (addresses)));
    }


    //  Puts the program that sets each band's state in memory, and the PC at
    //  its start.
    static void LoadBands (TestMachine & machine)
    {
        constexpr uint32_t  kBandCycles = kBandLines * kCyclesPerLine;
        constexpr uint32_t  kFirstDelay = 1530;     // the first change starts on line 23, after its first displayed cycle

        Program  program;
        Word     blankLoop   = 0;
        Word     displayLoop = 0;



        //  $C019 bit 7 is 1 while the beam is in the display.
        blankLoop = program.GetAddress();
        program.Emit   ({ 0x2C, 0x19, 0xC0 });      // BIT $C019
        program.Branch (0x30, blankLoop);           // BMI

        EmitSwitches (program, kStates[0]);

        displayLoop = program.GetAddress();
        program.Emit   ({ 0x2C, 0x19, 0xC0 });      // BIT $C019
        program.Branch (0x10, displayLoop);         // BPL

        program.Delay (kFirstDelay);

        for (int band = 1; band < kBandCount; band++)
        {
            program.Delay (EmitSwitches (program, kStates[band], kBandCycles));
        }

        program.Jump (blankLoop);
        program.Load (machine);
    }


    static std::vector<Byte> Save (TestMachine & machine)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = machine.GetStateStream().SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        return writer.GetBytes();
    }


    static void Load (TestMachine & machine, const std::vector<Byte> & state)
    {
        StateReader  reader (state);
        HRESULT      hr     = S_OK;



        hr = machine.GetStateStream().LoadState (reader);
        AssertSucceeded (hr, L"LoadState");
    }


    static void CheckSameLines (TestMachine & expected, TestMachine & actual)
    {
        for (int line = 0; line < Table::kLineCount; line++)
        {
            Assert::AreEqual (expected.GetScanlineSwitches().GetLineState (line), actual.GetScanlineSwitches().GetLineState (line), std::format (L"line {}", line).c_str());
        }
    }


    //  One switch on at cycle 1003 of the frame and off at cycle 6007. Line
    //  15 starts its display on cycle 1000 and line 16 on 1065, and line 92 on
    //  6005 and line 93 on 6070, so the switch is on for lines 16 to 92.
    static void CheckTwoChanges (const std::string & machineId, Word onAddress, Word offAddress, Byte onState)
    {
        constexpr uint32_t  kFirstDelay  = 1000;
        constexpr uint32_t  kSecondDelay = 5000;
        constexpr uint64_t  kRunCycles   = 13000;
        constexpr int       kFirstOn     = 16;
        constexpr int       kEndOn       = 93;

        TestMachine  machine (machineId, TestMachine::Slots::Empty);
        Program      program;
        Byte         expected = 0;



        program.Delay (kFirstDelay);
        program.Store (onAddress);
        program.Delay (kSecondDelay);
        program.Store (offAddress);
        program.Jump  (program.GetAddress());
        program.Load  (machine);

        Assert::AreEqual (0u, machine.GetVideoTiming()->GetCycleInFrame(), L"at the top of the frame");

        machine.GetRunner().RunCycles (kRunCycles);
        VideoFrameComposer::AdvanceToBeam (machine);

        for (int line = 0; line < Table::kLineCount; line++)
        {
            expected = (line >= kFirstOn && line < kEndOn) ? onState : static_cast<Byte> (0);

            Assert::AreEqual (expected, machine.GetScanlineSwitches().GetLineState (line), std::format (L"line {}", line).c_str());
        }
    }
};