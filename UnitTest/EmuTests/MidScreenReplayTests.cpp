#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "HResultAssert.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"
#include "Video/VideoFrameComposer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MidScreenReplayTests
//
//  History of a program that changes a display switch partway down the screen.
//  The live machine's frames are drawn and a replay's are not, and both have
//  the same state.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MidScreenReplayTests)
{
public:

    TEST_METHOD (ASplitScreenReplaysTheSame_IIe)
    {
        CheckReplay ("Apple2e", false);
    }


    //  At 4 MHz an instruction takes fewer of the machine's cycles than its
    //  bus-cycle estimate, so the estimate is ahead of the total between
    //  instructions.
    TEST_METHOD (ASplitScreenReplaysTheSame_IIcPlus)
    {
        CheckReplay ("Apple2cPlus", true);
    }


private:

    struct Sample
    {
        uint64_t           cycle     = 0;
        uint32_t           signature = 0;
        std::vector<Byte>  state;
    };


    //  Graphics, a delay, text, a shorter delay, and around again. The delays
    //  store to the zero page. A pass takes 11 cycles, not a multiple of 4, so
    //  at 4 MHz the frames end on different instructions.
    static void LoadProgram (TestMachine & machine)
    {
        static constexpr Word  kOrigin = 0x6000;
        static constexpr Byte  kCode[] =
        {
            0x8D, 0x50, 0xC0,       // 6000  STA $C050
            0xA9, 0xF0,             // 6003  LDA #$F0
            0x85, 0x06,             // 6005  STA $06
            0x86, 0x07,             // 6007  STX $07
            0xC6, 0x06,             // 6009  DEC $06
            0xD0, 0xFA,             // 600B  BNE $6007
            0x8D, 0x51, 0xC0,       // 600D  STA $C051
            0xA9, 0x5A,             // 6010  LDA #$5A
            0x85, 0x06,             // 6012  STA $06
            0x86, 0x07,             // 6014  STX $07
            0xC6, 0x06,             // 6016  DEC $06
            0xD0, 0xFA,             // 6018  BNE $6014
            0x4C, 0x00, 0x60,       // 601A  JMP $6000
        };



        machine.PowerCycle();

        //  A display switch has the MMU page main RAM in.
        machine.GetMemoryBus().ReadByte (0xC054);

        for (size_t i = 0; i < std::size (kCode); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (kOrigin + i), kCode[i]);
        }

        machine.GetCpu()->SetPC (kOrigin);
    }


    static Sample TakeSample (TestMachine & machine)
    {
        Sample  sample;



        VideoFrameComposer::AdvanceToBeam (machine);

        sample.cycle     = machine.GetCpu()->GetTotalCycles();
        sample.signature = machine.GetScanlineSwitches().GetSignature();
        sample.state     = ReverseSessionRig::Save (machine);

        return sample;
    }


    //  The frames are drawn where the keyframes are taken, a frame apart.
    static void CheckReplay (const std::string & machineId, bool isBusCycleAhead)
    {
        constexpr size_t     kFrames    = 24;
        TestMachine          machine    (machineId, TestMachine::Slots::Empty);
        ReverseController    controller (machine);
        std::vector<Sample>  samples;
        ReverseResult        result;
        HRESULT              hr         = S_OK;
        size_t               keyframes  = 0;
        size_t               splits     = 0;
        size_t               ahead      = 0;



        LoadProgram (machine);

        hr = controller.Start (ReverseSessionRig::MakeSettings (1));
        AssertSucceeded (hr, L"Start");

        for (size_t frame = 0; frame < kFrames; frame++)
        {
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);

            ahead += *machine.GetCpu()->GetBusCyclePtr() > machine.GetCpu()->GetTotalCycles() ? 1 : 0;
            samples.push_back (TakeSample (machine));

            splits += machine.GetScanlineSwitches().IsUniform() ? 0 : 1;
        }

        keyframes = controller.GetKeyframes().GetArena().GetCount();

        Assert::IsTrue   (splits > 0,                 L"the switch changed partway down the screen");
        Assert::AreEqual (isBusCycleAhead, ahead > 0, L"the bus-cycle estimate was ahead at the end of a frame");
        Assert::IsTrue   (keyframes >= kFrames / 2,   L"history has keyframes to check");

        hr = controller.GetSeeker().SeekToPosition (controller.GetSeeker().GetOldestPosition(), result);
        AssertSucceeded (hr, L"SeekToPosition oldest");

        hr = controller.GetSeeker().SeekToCycle (UINT64_MAX, result);
        AssertSucceeded (hr, L"SeekToCycle live");

        Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"no keyframe diverged");
        Assert::AreEqual (keyframes + 1, controller.GetKeyframes().GetArena().GetCount(), L"no keyframe was dropped, and there is one at live");

        for (const Sample & sample : samples)
        {
            hr = controller.GetSeeker().SeekToCycle (sample.cycle, result);
            AssertSucceeded (hr, L"SeekToCycle");

            Assert::AreEqual (sample.cycle, machine.GetCpu()->GetTotalCycles(), L"at the sample");
            Assert::IsTrue   (sample.state == ReverseSessionRig::Save (machine), std::format (L"the same state at cycle {}", sample.cycle).c_str());

            VideoFrameComposer::AdvanceToBeam (machine);
            Assert::AreEqual (sample.signature, machine.GetScanlineSwitches().GetSignature(), std::format (L"the same lines at cycle {}", sample.cycle).c_str());
        }
    }
};
